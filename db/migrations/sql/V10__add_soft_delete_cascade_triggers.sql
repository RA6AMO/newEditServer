-- V10: каскадный soft-delete/restore через триггеры.
-- Взаимодействие:
-- - details_catalog -> detail_images, blueprint_details, tech_process_catalog
-- - tech_process_catalog -> tech_process_versions
-- Примечание:
-- - tech_process_files не содержит is_deleted/deleted_at и не участвует в soft-каскаде.

-- Trigger function: cascade_soft_delete_from_details_catalog
-- Что делает:
-- - AFTER UPDATE OF is_deleted, deleted_at на details_catalog
--   каскадирует soft-delete/restore в дочерние таблицы:
--   detail_images, blueprint_details, tech_process_catalog.
-- - При soft-delete детям ставит is_deleted=true, deleted_at=now().
-- - При restore детям ставит is_deleted=false, deleted_at=NULL.
CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_details_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.detail_images d
       SET is_deleted = true,
           deleted_at = now()
     WHERE d.detail_id = NEW.id
       AND (d.is_deleted IS DISTINCT FROM true OR d.deleted_at IS NULL);

    UPDATE public.blueprint_details b
       SET is_deleted = true,
           deleted_at = now()
     WHERE b.detail_id = NEW.id
       AND (b.is_deleted IS DISTINCT FROM true OR b.deleted_at IS NULL);

    UPDATE public.tech_process_catalog t
       SET is_deleted = true,
           deleted_at = now()
     WHERE t.detail_id = NEW.id
       AND (t.is_deleted IS DISTINCT FROM true OR t.deleted_at IS NULL);
  ELSE
    UPDATE public.detail_images d
       SET is_deleted = false,
           deleted_at = NULL
     WHERE d.detail_id = NEW.id
       AND (d.is_deleted IS DISTINCT FROM false OR d.deleted_at IS NOT NULL);

    UPDATE public.blueprint_details b
       SET is_deleted = false,
           deleted_at = NULL
     WHERE b.detail_id = NEW.id
       AND (b.is_deleted IS DISTINCT FROM false OR b.deleted_at IS NOT NULL);

    UPDATE public.tech_process_catalog t
       SET is_deleted = false,
           deleted_at = NULL
     WHERE t.detail_id = NEW.id
       AND (t.is_deleted IS DISTINCT FROM false OR t.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_details_catalog ON public.details_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_details_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.details_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_details_catalog();

-- Trigger function: cascade_soft_delete_from_tech_process_catalog
-- Что делает:
-- - AFTER UPDATE OF is_deleted, deleted_at на tech_process_catalog
--   каскадирует soft-delete/restore в tech_process_versions.
-- - При soft-delete детям ставит is_deleted=true, deleted_at=now().
-- - При restore детям ставит is_deleted=false, deleted_at=NULL.
CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_tech_process_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.tech_process_versions v
       SET is_deleted = true,
           deleted_at = now()
     WHERE v.techc_process_id = NEW.global_id
       AND (v.is_deleted IS DISTINCT FROM true OR v.deleted_at IS NULL);
  ELSE
    UPDATE public.tech_process_versions v
       SET is_deleted = false,
           deleted_at = NULL
     WHERE v.techc_process_id = NEW.global_id
       AND (v.is_deleted IS DISTINCT FROM false OR v.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_tech_process_catalog ON public.tech_process_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_tech_process_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_tech_process_catalog();
