-- V11: каскадный soft-delete/restore для milling_tool_catalog -> milling_tool_images.
-- Взаимодействие:
-- - При soft-delete milling_tool_catalog каскадно помечает изображения.
-- - При restore milling_tool_catalog каскадно восстанавливает изображения.

-- Trigger function: cascade_soft_delete_from_milling_tool_catalog
-- Что делает:
-- - AFTER UPDATE OF is_deleted, deleted_at на milling_tool_catalog
--   каскадирует soft-delete/restore в milling_tool_images.
-- - При soft-delete детям ставит is_deleted=true, deleted_at=now().
-- - При restore детям ставит is_deleted=false, deleted_at=NULL.
CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_milling_tool_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.milling_tool_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.milling_tool_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_milling_tool_catalog ON public.milling_tool_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_milling_tool_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_milling_tool_catalog();
